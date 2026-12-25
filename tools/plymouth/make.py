#!/usr/bin/env python3
"""The Plymouth theme (boot screen): draws its images and puts the whole theme in a folder.

    make.py <folder>        then, as root: copy it over /usr/share/plymouth/themes/barch and limine-update (docs/machine.md)

Two sets of images: Dracula's, like Limine's, and in light/ One Light's for the day (clock.conf says which). The purple
is the same idea in both, so the light one takes Dracula's own light purple instead of the palette's accent."""
import json
import random
import shutil
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
PALETTES = json.loads((HERE.parents[1] / "quickshell/.config/quickshell/theme/palettes.json").read_text())
DARK = PALETTES["dracula"]
LIGHT = {**PALETTES["onelight"], "accent": "#644ac9"}
MONO = "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-%s.ttf"
PAIRS = 32          # barch.script's
GLYPH = 92          # px, for a screen of 2160 lines
LOCKED, OPEN = "\U000f033e", "\U000f033f"


def rgb(value):
    return tuple(int(value[i:i + 2], 16) for i in (1, 3, 5))


def mixed(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def text(s, font, color, size=None, spacing=0):
    """s in a transparent image: centered in `size`, or as wide as it is."""
    widths = [font.getlength(ch) + spacing for ch in s]
    ascent, descent = font.getmetrics()
    w = round(sum(widths) - spacing)
    w, h = size or (w + 8, ascent + descent)
    img = Image.new("RGBA", (w, h), (*color, 0))
    d = ImageDraw.Draw(img)
    x = (w - sum(widths) + spacing) / 2
    for ch, step in zip(s, widths):
        d.text((x, (h - ascent - descent) / 2), ch, font=font, fill=(*color, 255))
        x += step
    return img


def draw(out, palette):
    out.mkdir(parents=True, exist_ok=True)
    pair = ImageFont.truetype(MONO % "Medium", GLYPH)
    bold = ImageFont.truetype(MONO % "Bold", GLYPH)
    small = ImageFont.truetype(MONO % "Regular", 38)
    cell = (124, 124)
    accent, fg = rgb(palette["accent"]), rgb(palette["text"])
    rnd = random.Random(7)
    for n, value in enumerate(rnd.sample(range(256), PAIRS)):
        text(f"{value:02X}", pair, accent, cell).save(out / f"dim-{n}.png")
        text(f"{value:02X}", pair, mixed(accent, fg, 0.45), cell).save(out / f"lit-{n}.png")
    for n, ch in enumerate("BArch"):
        text(ch, bold, fg if n else accent, cell).save(out / f"letter-{n}.png")
    for name, s, color in (("decrypting", f"{LOCKED}  Decrypting disk", rgb(palette["subtext"])), ("unlocked", f"{OPEN}  Unlocked", rgb(palette["green"])),
                           ("locking", f"{LOCKED}  Locking disk", rgb(palette["subtext"])), ("password", "Disk password", rgb(palette["subtext"]))):
        text(s, small, color, spacing=2).save(out / f"label-{name}.png")

    # drawn four times bigger and reduced: Pillow's shapes have no antialiasing
    w, h, k = 640, 96, 4
    box = Image.new("RGBA", (w * k, h * k), (*accent, 0))
    ImageDraw.Draw(box).rounded_rectangle((k, k, (w - 1) * k, (h - 1) * k), 24 * k, fill=(*rgb(palette["crust"]), 255), outline=(*accent, 255), width=3 * k)
    box.resize((w, h), Image.LANCZOS).save(out / "box.png")
    dot = Image.new("RGBA", (16 * k, 16 * k), (*fg, 0))
    ImageDraw.Draw(dot).ellipse((k, k, 15 * k, 15 * k), fill=(*fg, 255))
    dot.resize((16, 16), Image.LANCZOS).save(out / "dot.png")


def main(out):
    draw(out, DARK)
    draw(out / "light", LIGHT)
    shutil.copy(HERE / "barch.plymouth", out)
    day = ", ".join(f"{c / 255:.3f}" for c in rgb(LIGHT["base"]))
    (out / "barch.script").write_text((HERE / "barch.script").read_text().replace("DAY_COLOR", day))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(Path(sys.argv[1]))
