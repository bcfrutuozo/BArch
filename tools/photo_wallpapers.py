#!/usr/bin/env python3
"""The photographic wallpapers: photos (and one painting) graded, some of them two pictures in one scene.

Usage: photo_wallpapers.py [scene ...]     writes wallpapers/<scene>/{primary,secondary}.jpg

Only needed to change a scene (a new one also goes in wallpapers/scenes.json): the finished pictures are in the repo and tools/make_wallpapers.py takes them from
there (with the film grain, added there because it would triple the size of the JPEGs). Needs numpy, scipy and Pillow. The
originals (SOURCES, about 50 MB, all public domain or CC0) are downloaded once to ~/.cache/barch/wallpaper-sources.
Lengths in the code are for a short side of 1080 px and are scaled to 4K with `k`.
"""
import os
import sys
import urllib.parse
import urllib.request

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, gaussian_filter1d, map_coordinates

F = np.float32
CACHE = os.path.expanduser("~/.cache/barch/wallpaper-sources")
OUT = os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "wallpapers")
COMMONS = "https://commons.wikimedia.org/wiki/Special:FilePath/"
SOURCES = {
    "fogline": COMMONS + "Misty Mornings (Unsplash).jpg",
    "peaks": COMMONS + "Cloudy sunrise in the mountains (Unsplash).jpg",
    "mount": COMMONS + "Misty morning mountain (Unsplash).jpg",
    "dusk": COMMONS + "Misty forest at dusk (Unsplash).jpg",
    "moonsea": COMMONS + "Ivan Konstantinovich Aivazovsky - A Moonlit Night at Sea, 1885.jpg",
    "crest": COMMONS + "Above The Clouds 1 (Unsplash).jpg",
    "summer": COMMONS + "Summer above the clouds (Unsplash).jpg",
    "mighty": COMMONS + "Mighty peak above clouds (Unsplash).jpg",
    "slope": COMMONS + "Misty coniferous forest on a slope (Unsplash).jpg",
    "moon": "https://images-assets.nasa.gov/image/PIA14011/PIA14011~orig.jpg",      # NASA/GSFC/Arizona State University
}


def source(name):
    path = f"{CACHE}/{name}.jpg"
    if not os.path.exists(path):
        os.makedirs(CACHE, exist_ok=True)
        scheme, rest = SOURCES[name].split("://")
        req = urllib.request.Request(f"{scheme}://{urllib.parse.quote(rest, safe='/:~')}", headers={"User-Agent": "wallpaper-tool/1.0"})
        with urllib.request.urlopen(req, timeout=120) as r, open(path + ".part", "wb") as f:
            f.write(r.read())
        os.replace(path + ".part", path)
    return Image.open(path)


def load(name, W, H, cx=.5, cy=.5, zoom=1.):
    """The largest W:H cut of a source (times zoom) centered at cx, cy, as 0..1."""
    im = source(name).convert("RGB")
    w, h = im.size
    cw, ch = (w, w * H / W) if w / h < W / H else (h * W / H, h)
    cw, ch = cw * zoom, ch * zoom
    x, y = min(max(cx * w - cw / 2, 0), w - cw), min(max(cy * h - ch / 2, 0), h - ch)
    return np.asarray(im.resize((W, H), Image.LANCZOS, box=(x, y, x + cw, y + ch)), F) / 255


def luma(a):
    return a @ np.array([.2126, .7152, .0722], F)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def color(h):
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], F) / 255


def screen(a, b):
    return 1 - (1 - a) * (1 - np.clip(b, 0, 1))


def curve(a, exposure, gamma):
    return np.clip(a * exposure, 0, None) ** gamma


def tone(a, shadows, lights, amount, saturation):
    """Split toning: the shadows towards one color, the lights towards another, brightness kept."""
    lum = luma(a)[..., None]
    a = lum + (a - lum) * saturation
    t = color(shadows) * (1 - lum) + color(lights) * lum
    t = t * (lum / np.maximum(luma(t)[..., None], 1e-3))
    return a * (1 - amount) + np.clip(t, 0, 1.2) * amount


def lens(a, spill, vignette):
    """Light spilling from the brightest parts and corners falling off."""
    H, W = a.shape[:2]
    k = min(W, H) / 1080
    hi = np.clip(luma(a) - .62, 0, 1)[..., None] * a

    def blur(s):
        # at a quarter of the size: the same picture for these radii, sixteen times less work
        small = np.stack([gaussian_filter(hi[::4, ::4, c], s * k / 4) for c in range(3)], -1)
        return np.stack([np.asarray(Image.fromarray(small[..., c]).resize((W, H), Image.BICUBIC)) for c in range(3)], -1)
    a = screen(a, blur(22) * spill * 3 * color("ffb48a") + blur(70) * spill)
    y, x = np.mgrid[0:H, 0:W].astype(F)
    r = ((x / W - .5) ** 2 + (y / H - .5) ** 2) * 2
    return a * (1 - vignette * r ** 1.2)[..., None]


def moon(W, H, cx, cy, r, turn):
    """The Moon at cx, cy with radius r (of the height): its light, what it covers, the distance from its edge."""
    m = np.asarray(source("moon").convert("L"), F) / 255
    y, x = np.mgrid[0:H, 0:W].astype(F)
    R = r * H
    dx, dy = (x - cx * W) / R, (y - cy * H) / R
    q = np.hypot(dx, dy)
    u, v = dx * np.cos(turn) - dy * np.sin(turn), dx * np.sin(turn) + dy * np.cos(turn)
    n = m.shape[0] / 2
    t = map_coordinates(gaussian_filter(m, .6), [n + v * n * .985, n + u * n * .985], order=1, mode="constant")
    a = np.clip((1 - q) * R / (1.6 * min(W, H) / 1080) + .5, 0, 1)
    return np.clip(.10 + t * 1.45, 0, 1) ** 1.25 * a, a, np.clip(q - 1, 0, None) * r


def skyline(is_sky, k):
    """What is above the first thing that is not sky, column by column."""
    blocked = gaussian_filter1d((~is_sky).astype(F), 2. * k, axis=0) > .6
    top = np.where(blocked.any(0), blocked.argmax(0), is_sky.shape[0])
    return gaussian_filter((np.arange(is_sky.shape[0])[:, None] < top[None] - k).astype(F), 1.2 * k)


def down(H):
    return np.linspace(0, 1, H, dtype=F)[:, None]


# ---- night: W, H, tall (the portrait monitor)

def moonmist(W, H, tall):
    k, y = min(W, H) / 1080, down(H)
    a = load("fogline", W, H, .4 if tall else .45, .52, .97)
    light, disc, d = moon(W, H, *((.52, .35, .17) if tall else (.63, .37, .30)), -.3)
    fog = step(.34, .80, gaussian_filter(luma(a), k))           # the trees are dark: the fog itself is the mask
    n = curve(a, 1.0, 1.35) * color("5a6a94") * .62 * (.42 + .75 * np.exp(-((y - .55) / .28) ** 2))[..., None]
    n = screen(n, (light * (.35 + .65 * (1 - step(.40, .62, y))) * fog)[..., None] * color("fff0dc"))
    glow = np.exp(-d / .06) * (1 - disc) * .20 + np.exp(-d / .38) * .17
    n = screen(n, (glow * fog)[..., None] * color("a9b4e6"))
    return lens(tone(n, "1b1d33", "fbe9da", .30, .9), .18, .28)


def alpsmoon(W, H, tall):
    k, y = min(W, H) / 1080, down(H)
    a = load("peaks", W, H, .74 if tall else .42, .5)
    sky = skyline((gaussian_filter(a[..., 0] - a[..., 2], 1.5 * k) > .10) | (y < .36), k) * (y < .5)      # warm above the ridges, as dark as them in the corners
    light, disc, d = moon(W, H, *((.5, .33, .15) if tall else (.60, .335, .235)), .4)
    n = curve(a, .80, 1.28)
    n = screen(n, (light * sky * (.40 + .60 * (1 - step(.12, .43, y))))[..., None] * color("ffe6c8") * .95)
    n = screen(n, (np.exp(-d / .13) * (1 - disc) * sky * .12)[..., None] * color("ffd2a0"))
    return lens(tone(n, "1a2140", "ffdcb4", .24, .92), .20, .28)


def mistpeak(W, H, tall):
    return lens(tone(curve(load("mount", W, H, .72 if tall else .5), .88, 1.25), "191c33", "d9d6f2", .45, .8), .15, .28)


def ember(W, H, tall):
    a = load("dusk", W, H, .32 if tall else 0., .42, .84)       # the cut leaves a power line out
    return lens(tone(curve(a, .86, 1.22), "1d1a38", "ffc9a6", .42, .70), .20, .28)


def moonsea(W, H, tall):
    return lens(tone(curve(load("moonsea", W, H, .55 if tall else .5, .46, .93), 1.12, 1.08), "14182c", "efe6c8", .18, .95), .25, .28)


# ---- day

def mistwood(W, H, tall):
    return lens(tone(curve(load("fogline", W, H, .4 if tall else .45, .52, .97), 1.02, .90), "34466a", "fbfbfd", .35, .75), .03, .08)


def snowcrest(W, H, tall):
    return lens(tone(curve(load("crest", W, H, .55 if tall else .5, .5, .97), 1.08, .86), "33466e", "fafcff", .30, .8), .04, .10)


def cloudsea(W, H, tall):
    return lens(tone(curve(load("summer", W, H, .6 if tall else .5), 1.15, .80), "445a86", "fff2e2", .28, .9), .08, .10)


def hillside(W, H, tall):
    return lens(tone(curve(load("slope", W, H, .4 if tall else .5, .42, .95), 1.05, .88), "30485c", "fdfcf8", .28, .75), .04, .08)


def paledaymoon(W, H, tall):
    k, y = min(W, H) / 1080, down(H)
    a = load("mighty", W, H, .54 if tall else .5, .50, .98)
    light, disc, d = moon(W, H, *((.5, .38, .17) if tall else (.56, .36, .30)), .2)
    sky = step(.42, .70, gaussian_filter(luma(a), 1.2 * k)) * (1 - step(.44, .62, y))       # behind the peak, sinking into the clouds
    n = curve(a, 1.03, .95) + ((light - .42) * disc * sky)[..., None] * color("fff4f0") * .55
    n = screen(n, (disc * sky * .16)[..., None] * color("fff2ea"))
    n = screen(n, (np.exp(-d / .1) * (1 - disc) * sky * .06)[..., None])
    return lens(tone(n, "3c4a72", "fff3ee", .20, .85), .05, .10)


SCENES = [moonmist, alpsmoon, mistpeak, ember, moonsea, mistwood, snowcrest, cloudsea, hillside, paledaymoon]


def main(argv):
    by_name = {f.__name__: f for f in SCENES}
    wanted = argv[1:] or list(by_name)
    unknown = [s for s in wanted if s not in by_name]
    if unknown:
        print("unknown scene(s):", ", ".join(unknown), "- one of:", ", ".join(by_name), file=sys.stderr)
        return 2
    for s in wanted:
        os.makedirs(f"{OUT}/{s}", exist_ok=True)
        for name, (W, H) in (("primary", (3840, 2160)), ("secondary", (2160, 3840))):
            a = by_name[s](W, H, H > W)
            Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(f"{OUT}/{s}/{name}.jpg", quality=90, subsampling=0, optimize=True)
        print("ok", s, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
