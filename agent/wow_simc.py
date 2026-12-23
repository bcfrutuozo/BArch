#!/usr/bin/env python3
"""SimulationCraft itself, for BArch Armory (agent/wow_sim.py): its official source, fetched and built outside the repo
(GPL 3, https://github.com/simulationcraft/simc), and the two addons that hand it the character's bags.

    wow_simc.py update    fetches the newest source and builds it when it changed (Linux; on Windows from build-windows.bat,
                          which has the compiler's environment); its data follow the game's hotfixes
    wow_simc.py addon     puts the official Simulationcraft addon (newest release) and BArch Export in the game's folder
"""
from __future__ import annotations

import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))       # python3 -I leaves it out
import wow_place  # noqa: E402

HOME = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share")) / "barch/simc"
SOURCE = "https://github.com/simulationcraft/simc.git"
BRANCH = "midnight"
RELEASE = "https://api.github.com/repos/simulationcraft/simc-addon/releases/latest"


def binary() -> Path:
    return Path(os.environ.get("BARCH_SIMC") or HOME / "build" / ("simc.exe" if sys.platform == "win32" else "simc"))


def season_profile(cls: str, spec: str, folder: Path = HOME / "src/profiles") -> dict:
    """SimulationCraft's own raid profile of the spec: {stats, talents, lines (consumables)}. Not every spec has one of the
    season yet: of an older one only the consumables serve."""
    title = lambda s: "_".join(w.capitalize() for w in re.split(r"[-_]", s))                                       # noqa: E731
    found = sorted(folder.glob(f"MID*/MID*_{title(cls)}_{title(spec)}.simc"), key=lambda p: int(re.search(r"MID(\d+)", p.name)[1]))
    if not found:
        return {}
    text = found[-1].read_text(encoding="utf-8")
    num = lambda n: int((re.search(rf"^# gear_{n}_rating=(\d+)", text, re.M) or [0, 0])[1])                       # noqa: E731
    now = max(int(re.search(r"MID(\d+)", p.name)[1]) for p in folder.glob("MID*")) == int(re.search(r"MID(\d+)", found[-1].name)[1])
    return {"stats": {} if not now else {"Critical Strike": num("crit"), "Haste": num("haste"), "Mastery": num("mastery"), "Versatility": num("versatility")},
            "talents": "" if not now else (re.search(r"^talents=([\w/+=]+)$", text, re.M) or ["", ""])[1],
            "lines": re.findall(r"^((?:potion|flask|food|augmentation|temporary_enchant)=[\w:/]+)$", text, re.M)}


def update() -> int:
    src, build = HOME / "src", HOME / "build"
    git = lambda *a: subprocess.run(["git", "-C", str(src), *a], check=True, capture_output=True, text=True).stdout.strip()   # noqa: E731
    if (src / ".git").is_dir():
        before = git("rev-parse", "HEAD")
        git("fetch", "--depth", "1", "origin", BRANCH)
        git("reset", "--hard", "FETCH_HEAD")
        if git("rev-parse", "HEAD") == before and binary().exists():
            print("SimulationCraft is up to date")
            return 0
    else:
        HOME.mkdir(parents=True, exist_ok=True)
        subprocess.run(["git", "clone", "--depth", "1", "-b", BRANCH, "--single-branch", SOURCE, str(src)], check=True)
    subprocess.run(["cmake", "-S", str(src), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_GUI=OFF",
                    "-DBUILD_TESTING=OFF", "-DSC_NO_NETWORKING=ON"], check=True)
    low = [] if sys.platform == "win32" else ["nice", "-n", "19"]
    subprocess.run([*low, "cmake", "--build", str(build), "-j", str(max(2, (os.cpu_count() or 4) // 2))], check=True)
    print(f"built {binary()}")
    return 0


def addon() -> int:
    addons = Path(wow_place.game_dir()) / "Interface/AddOns"
    if not addons.is_dir():
        print(f"no addons folder: {addons}", file=sys.stderr)
        return 1
    get = lambda u: urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "barch"}), timeout=30).read()      # noqa: E731, S310
    asset = next(a for a in json.loads(get(RELEASE))["assets"] if a["name"].endswith(".zip"))
    data = get(asset["browser_download_url"])
    if asset.get("digest") != "sha256:" + hashlib.sha256(data).hexdigest():
        print("the download does not match GitHub's digest", file=sys.stderr)
        return 1
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        if any(not n.startswith("Simulationcraft/") or ".." in n for n in z.namelist()):
            print("unexpected files in the addon's zip", file=sys.stderr)
            return 1
        z.extractall(addons)
    shutil.copytree(Path(__file__).resolve().parent / "wow_addon/BArchExport", addons / "BArchExport", dirs_exist_ok=True)
    print(f"{asset['name']} and BArch Export are in {addons}: close the game and open it again")
    return 0


if __name__ == "__main__":
    command = {"update": update, "addon": addon}.get(sys.argv[1] if len(sys.argv) == 2 else "")
    if not command:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(command())
