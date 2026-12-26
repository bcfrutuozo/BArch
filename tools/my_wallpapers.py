#!/usr/bin/env python3
"""The user's own wallpapers, next to the ten of the repo.

Usage: my_wallpapers.py add night|day [--name NAME] <picture>...
       my_wallpapers.py remove <id>
       my_wallpapers.py turn <id> on|off         whether it is one of those shown when all take turns (any photo)

A copy of each is kept in ~/.local/share/barch/wallpapers/<id>.jpg (upright, sRGB, without the camera's data such as
the place), so the file it came from can go; mine.json there is the list: {"scenes": [{id, label, side}], "out": [ids
that do not take turns]}. Outside the repo, which is public: the backup has them and the two systems hand them to each
other sealed (control/src/machine/settingsync.h). make_wallpapers.py, run here too, makes what goes on the screens.
Answers one line of JSON: {"ok": ..., "message" or "error": ..., "ids": [...]}.
"""
import contextlib
import hashlib
import io
import json
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import make_wallpapers as made  # noqa: E402

SIDES = {"night": "dark", "day": "light"}
SMALLEST, LONGEST = 720, 7680


class Refused(Exception):
    pass


def save(mine):
    os.makedirs(made.MINE, exist_ok=True)

    def put(path):
        with open(path, "w", encoding="utf-8") as f:
            json.dump(mine, f, indent=2, ensure_ascii=False)
            f.write("\n")
    made.write(f"{made.MINE}/mine.json", put)


def label(path):
    name = re.sub(r"[\s_-]+", " ", os.path.splitext(os.path.basename(path))[0]).strip()[:40].strip()
    return name[:1].upper() + name[1:] or "Mine"


def picture(data):
    """Upright, in sRGB, no larger than useful."""
    from PIL import Image, ImageCms, ImageOps
    try:
        im = Image.open(io.BytesIO(data))
        im.load()
    except Exception as e:
        raise Refused("not a picture this can read (HEIC has to be exported as JPEG)") from e
    profile = im.info.get("icc_profile")
    im = ImageOps.exif_transpose(im)
    if im.mode in ("RGBA", "LA", "PA") or "transparency" in im.info:
        im = Image.alpha_composite(Image.new("RGBA", im.size, "black"), im.convert("RGBA"))
        profile = None
    if min(im.size) < SMALLEST:
        raise Refused(f"too small for a 4K screen ({im.width}x{im.height})")
    if profile and im.mode == "RGB":
        with contextlib.suppress(ImageCms.PyCMSError, OSError):          # a broken profile: as if it had none
            im = ImageCms.profileToProfile(im, ImageCms.ImageCmsProfile(io.BytesIO(profile)), ImageCms.createProfile("sRGB"))
    im = im.convert("RGB")
    im.thumbnail((LONGEST, LONGEST), Image.LANCZOS)
    clean = Image.new("RGB", im.size)          # without what came along in im.info
    clean.paste(im)
    return clean


def add(side, files, name=None):
    mine, ids, errors = made.own(), [], []
    for path in files:
        try:
            with open(path, "rb") as f:
                data = f.read()
            scene = f"mine-{hashlib.sha256(data).hexdigest()[:10]}-{side}"
            if not any(s["id"] == scene for s in mine["scenes"]):
                im = picture(data)
                os.makedirs(made.MINE, exist_ok=True)
                made.write(f"{made.MINE}/{scene}.jpg", lambda p, im=im: im.save(p, "JPEG", quality=95, subsampling=0))
                mine["scenes"].append({"id": scene, "label": (name or label(path))[:40], "side": SIDES[side]})
            ids.append(scene)
        except (Refused, OSError) as e:
            errors.append(f"{os.path.basename(path)}: {e.strerror if isinstance(e, OSError) and e.strerror else e}")
    if ids:
        save(mine)
    if errors:
        raise Refused("; ".join(errors))
    return f"{len(ids)} added to the {side}", ids


def remove(scene):
    mine = made.own()
    if not any(s["id"] == scene for s in mine["scenes"]):
        raise Refused(f"not one of yours: {scene}")
    mine["scenes"] = [s for s in mine["scenes"] if s["id"] != scene]
    mine["out"] = [i for i in mine["out"] if i != scene]
    save(mine)
    with contextlib.suppress(FileNotFoundError):
        os.remove(f"{made.MINE}/{scene}.jpg")
    return "removed", [scene]


def turn(scene, on):
    mine, scenes = made.own(), made.catalog()["scenes"]
    this = next((s for s in scenes if s["id"] == scene), None)
    if not this:
        raise Refused(f"unknown wallpaper: {scene}")
    if not on and not any(s["side"] == this["side"] and s["id"] != scene and s.get("turn", True) for s in scenes):
        raise Refused("at least one photo has to stay in the rotation")
    mine["out"] = [i for i in mine["out"] if i != scene] + ([] if on else [scene])
    save(mine)
    return "in the rotation" if on else "out of the rotation", [scene]


def prepare():
    """The bar may be running the generator at this moment: after it."""
    out = os.path.join(os.path.expanduser("~"), "Pictures", "Wallpapers")
    until = time.monotonic() + 120
    with contextlib.redirect_stdout(sys.stderr):
        while (rc := made.main(["", out])) == 75 and time.monotonic() < until:
            time.sleep(0.5)
    if rc:
        raise Refused("kept, but preparing it for the screens failed")


def main(argv):
    try:
        if len(argv) > 3 and argv[1] == "add" and argv[2] in SIDES:
            rest, name = argv[3:], None
            if rest[0] == "--name":
                name, rest = (rest[1:2] or [""])[0], rest[2:]
            if not rest:
                raise Refused("no picture given")
            try:
                message, ids = add(argv[2], rest, name)
            except Refused:
                prepare()          # the others of the list
                raise
        elif len(argv) == 3 and argv[1] == "remove":
            message, ids = remove(argv[2])
        elif len(argv) == 4 and argv[1] == "turn" and argv[3] in ("on", "off"):
            message, ids = turn(argv[2], argv[3] == "on")
        else:
            print(__doc__, file=sys.stderr)
            return 2
        prepare()
    except Refused as e:
        print(json.dumps({"ok": False, "error": str(e)}))
        return 1
    print(json.dumps({"ok": True, "message": message, "ids": ids}))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
