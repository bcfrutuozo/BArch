#!/usr/bin/env python3
"""The boot menu's wallpaper: ciphertext around the name, the panel the menu sits in and its keys.

    limine-wallpaper.py <file.png>        then `sudo tools/limine-theme.py <file.png>` puts it in /boot

Limine draws only the menu's text, inside term_margin (limine-theme.py): the panel here is made to fit it."""
import json
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[1]
PALETTE = json.loads((ROOT / "quickshell/.config/quickshell/theme/palettes.json").read_text())["dracula"]
MONO = "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-%s.ttf"
W, H = 3840, 2160
PANEL = (1120, 610, 2720, 1550)
NAME_Y, KEYS_Y = 370, 1640
KEYS = (("↑↓", "select"), ("Enter", "boot / open"), ("S", "BIOS"))


def rgb(value):
    return tuple(int(value[i:i + 2], 16) for i in (1, 3, 5))


PURPLE, TEXT, SUBTEXT = rgb(PALETTE["accent"]), rgb(PALETTE["text"]), rgb(PALETTE["subtext"])
CYAN, PINK = rgb(PALETTE["ansi"]["regular"][6]), rgb(PALETTE["ansi"]["regular"][5])


def dimmed(color, amount):
    return tuple(round(min(255, v * amount)) for v in color)


def gradient(t):
    """Cyan, purple, pink."""
    t = max(0, min(1, t)) * 2
    a, b, t = (CYAN, PURPLE, t) if t < 1 else (PURPLE, PINK, t - 1)
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def blurred(img, radius):
    small = img.resize((W // 4, H // 4)).filter(ImageFilter.GaussianBlur(radius))
    return small.resize((W, H), Image.BICUBIC)


def aurora():
    """The light behind the name."""
    img = Image.new("RGB", (W // 8, H // 8))
    d = ImageDraw.Draw(img)
    for box, color, amount in (((130, 5, 350, 105), PURPLE, .24), ((270, 20, 410, 100), PINK, .13), ((70, 20, 210, 100), CYAN, .08)):
        d.ellipse(box, fill=dimmed(color, amount))
    return img.filter(ImageFilter.GaussianBlur(34)).resize((W, H), Image.BICUBIC)


def ciphertext():
    img = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(MONO % "Medium", 46)
    rnd = random.Random(11)
    step_x, step_y = 96, 78
    for row in range(H // step_y + 1):
        for col in range(W // step_x + 1):
            x, y = (col + .5) * step_x, (row + .5) * step_y
            far = math.hypot((x - W / 2) / (W / 2), (y - H / 2) / (H / 2) * .9)      # nothing in the middle
            amount = max(0, min(1, (far - .55) / .7)) ** 1.25 * .62 * rnd.uniform(.4, 1.15)
            if rnd.random() < .025 and far > .7:
                amount = .95
            if amount > .01:
                d.text((x, y), f"{rnd.randrange(256):02X}", font=font, anchor="mm",
                       fill=dimmed(gradient(x / W * .75 + y / H * .25), amount))
    return img


def panel(img):
    glow = Image.new("RGB", (W, H))
    ImageDraw.Draw(glow).rounded_rectangle(PANEL, 36, outline=dimmed(PURPLE, .6), width=10)
    img = ImageChops.add(img, blurred(glow, 9))
    mask = Image.new("L", (W, H))
    ImageDraw.Draw(mask).rounded_rectangle(PANEL, 36, fill=235)
    img.paste((13, 13, 20), (0, 0, W, H), mask)
    line = Image.new("RGB", (W, 1))
    for x in range(W):
        line.putpixel((x, 0), dimmed(gradient((x - PANEL[0]) / (PANEL[2] - PANEL[0])), 1))
    mask = Image.new("L", (W, H))
    ImageDraw.Draw(mask).rounded_rectangle(PANEL, 36, outline=255, width=4)
    img.paste(line.resize((W, H)), (0, 0), mask)
    return img


def name(img):
    font = ImageFont.truetype(MONO % "Bold", 250)
    x = (W - font.getlength("BArch")) / 2
    glow = Image.new("RGB", (W, H))
    ImageDraw.Draw(glow).text((x, NAME_Y), "B", font=font, fill=PURPLE, anchor="lm")
    img = ImageChops.add(img, blurred(glow, 10))
    d = ImageDraw.Draw(img)
    d.text((x, NAME_Y), "B", font=font, fill=PURPLE, anchor="lm")
    d.text((x + font.getlength("B"), NAME_Y), "Arch", font=font, fill=TEXT, anchor="lm")
    return img


def keys(img):
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(MONO % "Medium", 40)
    pad, gap, apart = 44, 20, 70
    x = (W - sum(font.getlength(k) + pad + gap + font.getlength(s) + apart for k, s in KEYS) + apart) / 2
    for key, does in KEYS:
        w = font.getlength(key) + pad
        d.rounded_rectangle((x, KEYS_Y - 34, x + w, KEYS_Y + 34), 14, fill=(22, 22, 31), outline=PURPLE, width=3)
        d.text((x + w / 2, KEYS_Y), key, font=font, fill=PURPLE, anchor="mm")
        x += w + gap
        d.text((x, KEYS_Y), does, font=font, fill=SUBTEXT, anchor="lm")
        x += font.getlength(does) + apart


def main(out):
    img = name(panel(ImageChops.add(aurora(), ciphertext())))
    keys(img)
    out.parent.mkdir(parents=True, exist_ok=True)
    img.save(out, optimize=True)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(Path(sys.argv[1]))
