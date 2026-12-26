#!/usr/bin/env python3
"""The wallpapers of this machine: from the repo's wallpapers/ to ~/Pictures/Wallpapers.

Usage: make_wallpapers.py <folder> [scene ...]     only what is missing or older than the repo's; a scene named is made anyway

wallpapers/scenes.json is the catalog: ten photos, five for the dark mode and five for the light one (`side`), and how
many `minutes` each one stays when they rotate. Each goes to <folder>/<scene>/:
  primary.png          3840x2160, the landscape monitor
  secondary.png        2160x3840, the portrait one
  primary-lock.png     960x540, already blurred, for the lock screen (a 4K PNG blurred there cost 100 ms at each lock)
  secondary-lock.png   540x960
  thumb.png            480x270, for the pickers
The user's own (my_wallpapers.py, one picture each, cropped around its middle for each monitor) come after the ten, as they
are, without grain. <folder>/scenes.json is the catalog of the ones that are ready. The film grain is added here: in the repo's JPEGs it
would triple their size, and it hides their 8-bit steps. Which photo is on the screen is worked out by its readers
(quickshell/wallpaper/pick.js, control/src/themetray/scenepick.h). The pictures themselves: photo_wallpapers.py.

It also takes away what this script drew until 2026-12-25: a folder of scenes per palette.
"""
import json
import os
import sys
from concurrent.futures import ProcessPoolExecutor

SOURCE = os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "wallpapers")
MINE = os.path.join(os.path.expanduser("~"), ".local", "share", "barch", "wallpapers")
SIZES = {"primary": (3840, 2160), "secondary": (2160, 3840)}
MADE = ("primary.png", "secondary.png", "primary-lock.png", "secondary-lock.png", "thumb.png")
LOCK_SCALE, LOCK_BLUR = 4, 4
THUMB = (480, 270)


def own():
    """mine.json: the user's photos, and the ones (of the repo too) that do not take turns."""
    try:
        with open(f"{MINE}/mine.json", encoding="utf-8") as f:
            o = json.load(f)
    except (OSError, ValueError):
        o = {}
    return {"scenes": list(o.get("scenes") or []), "out": list(o.get("out") or [])}


def catalog():
    with open(f"{SOURCE}/scenes.json", encoding="utf-8") as f:
        cat = json.load(f)
    mine = own()
    cat["scenes"] += [{"id": s["id"], "label": s["label"], "description": "Yours", "side": s["side"], "mine": True}
                      for s in mine["scenes"] if os.path.exists(f"{MINE}/{s['id']}.jpg")]
    for s in cat["scenes"]:
        if s["id"] in mine["out"]:
            s["turn"] = False
    return cat


def source(scene, name):
    return f"{MINE}/{scene}.jpg" if scene.startswith("mine-") else f"{SOURCE}/{scene}/{name}.jpg"


def write(path, put):
    """Whole or not at all: the bar may be reading the one before."""
    put(path + ".new")
    os.replace(path + ".new", path)


def stale(out, scene):
    try:
        done = min(os.path.getmtime(f"{out}/{scene}/{n}") for n in MADE)
    except OSError:
        return True
    return done < max(os.path.getmtime(source(scene, n)) for n in SIZES)


def make(out, scene, name, dark):
    import numpy as np
    from PIL import Image, ImageEnhance, ImageFilter, ImageOps
    W, H = SIZES[name]
    with Image.open(source(scene, name)) as im:
        img = ImageOps.fit(im.convert("RGB"), (W, H), Image.LANCZOS)
    if not scene.startswith("mine-"):
        a = np.asarray(img, dtype=np.float32)
        rng = np.random.default_rng(7)
        g = Image.fromarray(rng.normal(128, 40, (H, W)).clip(0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.1))
        g = np.asarray(g, dtype=np.float32) - 128
        lum = a.mean(-1) / 255
        amount = (2.6 if dark else 2.0) * (0.35 + 1.1 * np.sqrt(lum * (1 - lum)))
        a = a + (g / g.std() * amount)[..., None] + rng.uniform(-0.5, 0.5, a.shape).astype(np.float32)
        img = Image.fromarray(a.clip(0, 255).astype(np.uint8))
    folder = f"{out}/{scene}"
    if name == "primary":
        write(f"{folder}/thumb.png", lambda p: img.resize(THUMB, Image.LANCZOS).save(p, "PNG"))
    small = img.resize((W // LOCK_SCALE, H // LOCK_SCALE), Image.LANCZOS).filter(ImageFilter.GaussianBlur(LOCK_BLUR))
    if dark:
        small = ImageEnhance.Brightness(small).enhance(0.9)
    write(f"{folder}/{name}-lock.png", lambda p: small.save(p, "PNG"))
    write(f"{folder}/{name}.png", lambda p: img.save(p, "PNG"))
    return f"{scene}/{name}"


def retire(out):
    """The folders per palette of before (known by the "palette" in their scenes.json) and the photos/ they shared: only
    the files the old script wrote, so anything put there by hand keeps its folder."""
    old = [f"{out}/photos"]
    for d in os.listdir(out):
        try:
            with open(f"{out}/{d}/scenes.json", encoding="utf-8") as f:
                if "palette" in json.load(f):
                    old.append(f"{out}/{d}")
        except (OSError, ValueError, TypeError):
            continue
    for d in old:
        if not os.path.isdir(d):
            continue
        for scene in os.listdir(d):
            if os.path.isdir(f"{d}/{scene}"):
                for n in MADE:
                    if os.path.exists(f"{d}/{scene}/{n}"):
                        os.remove(f"{d}/{scene}/{n}")
                if not os.listdir(f"{d}/{scene}"):
                    os.rmdir(f"{d}/{scene}")
        if set(os.listdir(d)) <= {"scenes.json"}:
            if os.path.exists(f"{d}/scenes.json"):
                os.remove(f"{d}/scenes.json")
            os.rmdir(d)
            print("removed", d)


def forget(out, scenes):
    """What was made for the user's photos that are gone from the list."""
    for d in os.listdir(out):
        if d.startswith("mine-") and d not in scenes and os.path.isdir(f"{out}/{d}"):
            for n in MADE:
                if os.path.exists(f"{out}/{d}/{n}"):
                    os.remove(f"{out}/{d}/{n}")
            if not os.listdir(f"{out}/{d}"):
                os.rmdir(f"{out}/{d}")


def workers():
    """Each 4K picture takes about 1 GB while it is made; small virtual machines exist."""
    try:
        with open("/proc/meminfo") as f:
            kb = int(next(line for line in f if line.startswith("MemAvailable")).split()[1])
    except (OSError, StopIteration, ValueError):
        kb = 8 << 20
    return max(1, min(os.cpu_count() or 1, 6, kb // (1536 << 10)))


def main(argv):
    if len(argv) < 2 or argv[1].startswith("-"):
        print(__doc__, file=sys.stderr)
        return 2
    out, asked = argv[1].rstrip("/\\"), argv[2:]
    cat = catalog()
    scenes = {s["id"]: s for s in cat["scenes"]}
    unknown = [s for s in asked if s not in scenes]
    if unknown:
        print("unknown scene(s):", ", ".join(unknown), "- one of:", ", ".join(scenes), file=sys.stderr)
        return 2
    os.makedirs(out, exist_ok=True)
    # one at a time: the bar takes 75 as "another is running" (the lock goes away with the process)
    lock = open(os.path.join(out, ".lock"), "w")
    try:
        if os.name == "nt":
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        print("another make_wallpapers.py is writing to", out, file=sys.stderr)
        return 75
    cat = catalog()          # again: the list may have changed while another one ran
    scenes = {s["id"]: s for s in cat["scenes"]}
    todo = [s for s in scenes if s in asked or stale(out, s)]
    for s in todo:
        os.makedirs(f"{out}/{s}", exist_ok=True)
    if todo:
        jobs = [(out, s, n, scenes[s]["side"] == "dark") for s in todo for n in SIZES]
        with ProcessPoolExecutor(max_workers=workers()) as pool:
            for done in pool.map(make, *zip(*jobs)):
                print("ok", done, flush=True)
    text = json.dumps(cat, indent=2) + "\n"
    try:
        with open(f"{out}/scenes.json", encoding="utf-8") as f:
            same = f.read() == text
    except OSError:
        same = False
    if not same:
        def put(p):
            with open(p, "w", encoding="utf-8") as f:
                f.write(text)
        write(f"{out}/scenes.json", put)
    retire(out)
    forget(out, scenes)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
